<?php
/**
 * @file
 * Administration pages for Message Popover Notices.
 */

/**
 * Page callback: lists the notices.
 */
function message_popover_notices_list() {
  $base = 'admin/config/user-interface/message-popover-notices';
  $role_names = user_roles(TRUE);
  $today = format_date(REQUEST_TIME, 'custom', 'Y-m-d');
  $rows = [];
  foreach (db_query('SELECT * FROM {message_popover_notice} ORDER BY id DESC') as $notice) {
    message_popover_notices_unpack($notice);
    $audience = message_popover_notices_audience($notice);
    $confirmed = count(array_filter($audience, function ($person) {
      return !empty($person->confirmed);
    }));
    if (!$notice->status) {
      $state = t('Off');
    }
    elseif ($notice->start_date !== '' && $notice->start_date > $today) {
      $state = t('Starts @date', ['@date' => $notice->start_date]);
    }
    elseif ($notice->end_date !== '' && $notice->end_date < $today) {
      $state = t('Ended @date', ['@date' => $notice->end_date]);
    }
    else {
      $state = $notice->end_date !== '' ? t('Showing until @date', ['@date' => $notice->end_date]) : t('Showing');
    }
    $links = [
      'edit' => [
        'title' => t('Edit'),
        'href' => "$base/$notice->id/edit",
      ],
      'confirmations' => [
        'title' => t('Confirmations'),
        'href' => "$base/$notice->id/confirmations",
      ],
      'delete' => [
        'title' => t('Delete'),
        'href' => "$base/$notice->id/delete",
      ],
    ];
    $rows[] = [
      check_plain($notice->title),
      check_plain(implode(', ', array_intersect_key($role_names, array_flip($notice->roles)))),
      $state,
      l(t('@done of @all', ['@done' => $confirmed, '@all' => count($audience)]), "$base/$notice->id/confirmations"),
      [
        'data' => [
          '#type' => 'operations',
          '#links' => $links,
        ],
      ],
    ];
  }
  return [
    '#theme' => 'table',
    '#header' => [
      t('Title'),
      t('Shown to'),
      t('Status'),
      t('Confirmed'),
      t('Operations'),
    ],
    '#rows' => $rows,
    '#empty' => t('There are no notices yet.'),
  ];
}

/**
 * Lists the active accounts a notice is for.
 *
 * @param object $notice
 *   The notice.
 *
 * @return array
 *   Objects with uid, name and confirmed (a timestamp, or NULL).
 */
function message_popover_notices_audience($notice) {
  if (!$notice->roles) {
    return [];
  }
  $query = db_select('users', 'u');
  $query->leftJoin('message_popover_notice_confirm', 'c', 'c.uid = u.uid AND c.notice_id = :id', [':id' => $notice->id]);
  $query->fields('u', ['uid', 'name'])->fields('c', ['confirmed']);
  $query->condition('u.status', 1)->condition('u.uid', 0, '>')->orderBy('u.name');
  // Every account is authenticated, but that role is not stored.
  if (!in_array(BACKDROP_AUTHENTICATED_ROLE, $notice->roles)) {
    $roles = db_select('users_roles', 'r')->fields('r', ['uid'])->condition('r.role', $notice->roles, 'IN');
    $query->condition('u.uid', $roles, 'IN');
  }
  return $query->execute()->fetchAllAssoc('uid');
}

/**
 * Page callback: shows who has and has not confirmed a notice.
 */
function message_popover_notices_confirmations($notice) {
  backdrop_set_title(t('Confirmations: @title', ['@title' => $notice->title]), PASS_THROUGH);
  $rows = [];
  foreach (message_popover_notices_audience($notice) as $person) {
    $rows[] = [
      l($person->name, 'user/' . $person->uid),
      $person->confirmed ? format_date($person->confirmed, 'short') : t('Not yet'),
    ];
  }
  return [
    '#theme' => 'table',
    '#header' => [t('Name'), t('Confirmed')],
    '#rows' => $rows,
    '#empty' => t('Nobody has the chosen roles.'),
  ];
}

/**
 * Form constructor for adding or editing a notice.
 *
 * @see message_popover_notices_edit_form_validate()
 * @see message_popover_notices_edit_form_submit()
 */
function message_popover_notices_edit_form($form, &$form_state, $notice = NULL) {
  $form['title'] = [
    '#type' => 'textfield',
    '#title' => t('Title'),
    '#default_value' => $notice ? $notice->title : '',
    '#maxlength' => 255,
    '#required' => TRUE,
  ];
  $form['message'] = [
    '#type' => 'text_format',
    '#title' => t('Message'),
    '#default_value' => $notice ? $notice->message : '',
    '#format' => $notice ? $notice->format : NULL,
    '#rows' => 6,
    '#required' => TRUE,
  ];
  $form['roles'] = [
    '#type' => 'checkboxes',
    '#title' => t('Show to'),
    '#options' => array_map('check_plain', user_roles(TRUE)),
    '#default_value' => $notice ? $notice->roles : [],
    '#description' => t('Anyone with at least one of these roles is asked to confirm.'),
    '#required' => TRUE,
  ];
  $form['start_date'] = [
    '#type' => 'html_date',
    '#title' => t('First day'),
    '#default_value' => $notice ? $notice->start_date : '',
    '#description' => t('Leave empty to start straight away.'),
  ];
  $form['end_date'] = [
    '#type' => 'html_date',
    '#title' => t('Last day'),
    '#default_value' => $notice ? $notice->end_date : '',
    '#description' => t('Leave empty to keep showing it until everyone has confirmed.'),
  ];
  $form['status'] = [
    '#type' => 'checkbox',
    '#title' => t('Show this notice'),
    '#default_value' => $notice ? $notice->status : 1,
  ];
  $form['actions']['#type'] = 'actions';
  $form['actions']['submit'] = [
    '#type' => 'submit',
    '#value' => t('Save notice'),
  ];
  return $form;
}

/**
 * Form validation handler for message_popover_notices_edit_form().
 */
function message_popover_notices_edit_form_validate($form, &$form_state) {
  $values = $form_state['values'];
  if ($values['start_date'] && $values['end_date'] && $values['end_date'] < $values['start_date']) {
    form_set_error('end_date', t('The last day is before the first day.'));
  }
}

/**
 * Form submission handler for message_popover_notices_edit_form().
 */
function message_popover_notices_edit_form_submit($form, &$form_state) {
  $values = $form_state['values'];
  $record = [
    'title' => $values['title'],
    'message' => $values['message']['value'],
    'format' => $values['message']['format'],
    'roles' => json_encode(array_values(array_filter($values['roles']))),
    'start_date' => (string) $values['start_date'],
    'end_date' => (string) $values['end_date'],
    'status' => (int) $values['status'],
  ];
  if (!empty($form_state['build_info']['args'][0])) {
    db_update('message_popover_notice')
      ->fields($record)
      ->condition('id', $form_state['build_info']['args'][0]->id)
      ->execute();
  }
  else {
    db_insert('message_popover_notice')
      ->fields($record + ['created' => REQUEST_TIME])
      ->execute();
  }
  backdrop_set_message(t('The notice has been saved.'));
  $form_state['redirect'] = 'admin/config/user-interface/message-popover-notices';
}

/**
 * Form constructor for deleting a notice.
 *
 * @see message_popover_notices_delete_form_submit()
 */
function message_popover_notices_delete_form($form, &$form_state, $notice) {
  return confirm_form($form,
    t('Are you sure you want to delete the notice %title?', ['%title' => $notice->title]),
    'admin/config/user-interface/message-popover-notices',
    t('The record of who confirmed it is deleted too. This action cannot be undone.'),
    t('Delete')
  );
}

/**
 * Form submission handler for message_popover_notices_delete_form().
 */
function message_popover_notices_delete_form_submit($form, &$form_state) {
  $notice = $form_state['build_info']['args'][0];
  db_delete('message_popover_notice_confirm')->condition('notice_id', $notice->id)->execute();
  db_delete('message_popover_notice')->condition('id', $notice->id)->execute();
  backdrop_set_message(t('The notice has been deleted.'));
  $form_state['redirect'] = 'admin/config/user-interface/message-popover-notices';
}
